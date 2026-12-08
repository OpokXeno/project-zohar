/* The game's tester actions of the debug overlay (x1_debug_actions.h).
 *
 * Every action runs at the field gate and calls the functions that the game's own menus,
 * scripts or debug menu call for the same change:
 *   travel        Runtime.jump_sub, as the debug menu's Run CF and Run event rows
 *   battle        the battle configuration screen's settings (as the port's battle entry,
 *                 control_entry.c), then the field's own way into and out of a battle
 *                 (GameModeCfMain's encounter path), which brings the field back as it was
 *   party         the party functions of the scripts' natives and of the main menu
 *   character     calcLvSet and calcLvUp (the settlement screen's level-up), the player
 *                 record's points with the caps of calcResultSub, CharactorAllRecovery
 *   money, items  dataMoneyBoxInc and Dec, MenuBoxInc and Dec as the shop buys and sells
 *   play time     the play time record and PartyTimePauseEnd, as a pause ends
 *   save          GameStateSave and MenuFileMain(0), as a save point does */
#include "x1_debug_actions.h"
#include "x1_autosave.h"

#include "x1_battle_pilot.h"
#include "x1_boot.h"
#include "x1_files.h"
#include "x1_overlay.h"
#include "x1_run_report.h"
#include "main/data.h"
#include "main/game.h"
#include "main/game_loop_state.h"
#include "main/Undulate.h"
#include "main/map_1.h"
#include "main/menu_1.h"
#include "main/party.h"
#include "main/runtime.h"
#include "main/save_block.h"
#include "main/msg_init.h"
#include "main/twsys_init.h"
#include "main/vibration.h"
#include "main/xgl_cd.h"
#include "main/xgl_sound.h"

#include "zohar/zdbg_content.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zp.h"
#include "zohar/zstr.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#undef printf

/* main/xgl_mc.c, main/menu_system.c */
extern unsigned char x1_SaveData[];
extern XglClock x1__CountTime;

/* main/menu_1.c, main/menu_para_pt_rate_get.c, main/window_tex_load.c */
const char *x1_MenuCharNameGet(unsigned int charId);
int x1_MenuScenarioNoGet(void);
int x1_MenuBoxInc(unsigned int index);
int x1_MenuBoxDec(unsigned int index);
int x1_MenuCharLeaderMask(unsigned short chrNo);
extern int x1_MenuScenarioNo;
void x1_CharactorAllRecovery(void);
void x1_AgwsAllRecovery(void);

/* main/create_evt_item_get_task.c, main/look_at_player.c, main/file.c */
const char *x1_GetItemName(int category, int id);
char *x1_dataEvtItmNameGet(int index);
void x1_GameCfPlayerLoadResource(int use_cache);
int x1_MenuFileMain(int mode);

/* main/party.c */
int x1_PartyAttackerCheck(int id);
int x1_PartyAttackerSet(int slot_index, int party_id, int attack_position);

/* main/runtime.c */
void x1_Java_xeno_util_Runtime_minigameExec__I(JThread *thread, VMSlot *arguments, VMSlot *result);

/* ov01: the battle entry's settings and the records of the characters. */
void x1_battleProc(void);
int x1_battleRetCodeGet(void);
void x1_thinkNoSet(int no);
void x1_monsSetNoSet(int monsSetNo);
void x1_mapNoSet(int mapNo);
void x1_cfEncountSet(u8 cfEncount);
void x1_cfEventSet(u8 cfEvent);
void x1_plUnitTblSet(int index, int partyId, int attackPosition);
void x1_dataThinkLoad(int thinkNo);
void x1_thinkFileSet(const void *file, int size);
void x1_debugBattleSwitchSet(int plMuteki, int enMuteki, int plIchigeki);
void x1_debugItemSet(void);
void x1_debugEtherSet(void);
void x1_debugSkillSet(void);
int x1_debugEquSet(void);
int x1_calcLvSet(int cid, int level);
int x1_calcLvUp(int cid, int exp, char *res);
int x1_unitAgwsPilotGet(int agwsId);
void *x1_dataUnitOrgGet(int unitOrgId);
struct PlCharacter *x1_dataPlChaGet(int cid);
struct CalcCharParaData *x1_calcTotalParaMenu(int charaId, int *attack, int *defense);

/* main/game.c, main/nml.c, main/xgl_font.c, main/window_tex_load.c, main/set_motion.c, main/map_2.c:
 * the field's encounter path. */
void x1_Game_Data_Push(void);
void x1_Game_Data_Pop(void);
void x1_nmlModelSendSignalStartBattle(void);
void x1_xglFontLoad(int font, int mode);
int x1_WindowTexLoad(unsigned char *buffer, unsigned int request);
void x1_Actor_LookAt_Init(Actor *actors);
void x1_MAP_updateUnit(void);
extern Actor x1_actor[];

/* The frames the player blinks after a battle of the field (GameModeCfMain), during which field
 * enemies do not start another one. */
#define BATTLE_RETURN_FLASH_FRAMES 0x4B

/* The overlay of the field and the battle. */
#define OVERLAY_FIELD 1

/* Party ids: the characters 1 to 11 (4 is not used), the A.G.W.S. 17 to 32. */
#define MEMBER_FIRST 1
#define MEMBER_LAST_FRIEND 7 /* friend_mask covers 1 to 7 */
#define MEMBER_LAST_CHARACTER 11
#define MEMBER_UNUSED 4
#define AGWS_FIRST 17
#define AGWS_LAST 29

/* The caps of the player record (calcResultSub) and of the play time (PartyTimeLimitCheck: 5
 * days, 3 hours, 59 minutes and 59 seconds of the day count, 99:59:59 as the menus show it). */
#define EXP_MAX 9999999
#define POINTS_MAX 9999
#define PLAY_HOURS_MAX 99
#define SECONDS_PER_DAY 86400

/* The sizes of the original's item name tables (ov01/data_eth_name_get.c): ids above them have
 * no name and the name getters do not check them. Event items are the 255 cells of EvtItemTbl. */
#define ITEM_NAMES 72
#define WEAPON_NAMES 114
#define AMMO_NAMES 178
#define ACCESSORY_NAMES 180
#define EVENT_ITEM_NAMES 255

/* The size of the work record calcLvUp writes the learned specs into. */
#define LEVEL_UP_RESULT_WORDS 15

static int log_channel(void) {
    static int channel = -1;
    if (channel < 0)
        channel = zlog_channel("debug.action");
    return channel;
}

/* ---- Text ---- */

void x1_debug_format(char *text, size_t size, int english, const char *key, const char *const *args, int count) {
    const char *source = english ? zstr_english(key) : zstr_get(key);
    size_t used = 0;

    if (size == 0)
        return;
    if (!source)
        source = key;
    while (*source && used + 1 < size) {
        if (source[0] == '{' && source[1] >= '1' && source[1] <= '9' && source[2] == '}' && source[1] - '1' < count) {
            const char *arg = args[source[1] - '1'] ? args[source[1] - '1'] : "";
            /* An argument that starts with X1_DEBUG_KEY_ARG is itself a key, put in the same
             * language as the sentence. */
            if (arg[0] == X1_DEBUG_KEY_ARG[0]) {
                const char *word = english ? zstr_english(arg + 1) : zstr_get(arg + 1);
                arg = word ? word : arg + 1;
            }
            while (*arg && used + 1 < size)
                text[used++] = *arg++;
            source += 3;
        } else if ((source[0] == '{' && source[1] == '{') || (source[0] == '}' && source[1] == '}')) {
            text[used++] = source[0];
            source += 2;
        } else {
            text[used++] = *source++;
        }
    }
    text[used] = 0;
}

/* The last result sentences in English with the same sentence in the reader's language: the
 * log and the run report keep the English one, a panel shows the other. */
#define TRANSLATED_RESULTS 32

static struct {
    char english[256];
    char translated[256];
} sTranslated[TRANSLATED_RESULTS];
static int sTranslatedNext;

void x1_debug_result(char *result, size_t size, const char *key, const char *const *args, int count) {
    int slot = sTranslatedNext;

    x1_debug_format(result, size, 1, key, args, count);
    snprintf(sTranslated[slot].english, sizeof(sTranslated[slot].english), "%s", result);
    x1_debug_format(sTranslated[slot].translated, sizeof(sTranslated[slot].translated), 0, key, args, count);
    sTranslatedNext = (slot + 1) % TRANSLATED_RESULTS;
}

const char *x1_debug_result_translated(const char *english) {
    int i;

    for (i = 0; english && i < TRANSLATED_RESULTS; i++) {
        int slot = (sTranslatedNext + TRANSLATED_RESULTS - 1 - i) % TRANSLATED_RESULTS;
        if (sTranslated[slot].english[0] && strcmp(sTranslated[slot].english, english) == 0)
            return sTranslated[slot].translated;
    }
    return english;
}

/* The result sentence of an action: English for the log and the run report, and kept in the
 * reader's language for the panels. */
static void result_text(char *result, size_t size, const char *key, const char *const *args, int count) {
    x1_debug_result(result, size, key, args, count);
}

/* A game text without the font's control codes: the bytes below 0x20 (style and colour
 * escapes, with the byte that follows them) and those above 0x7E are left out. */
static void plain_name(char *out, size_t size, const char *name) {
    size_t used = 0;
    const unsigned char *c = (const unsigned char *)name;

    if (size == 0)
        return;
    while (c && *c && used + 1 < size) {
        if (*c < 0x20) {
            c++;
            if (*c)
                c++;
            continue;
        }
        if (*c <= 0x7E)
            out[used++] = (char)*c;
        c++;
    }
    while (used > 0 && out[used - 1] == ' ')
        used--;
    out[used] = 0;
}

void x1_debug_plain_text(char *out, size_t size, const char *text) {
    plain_name(out, size, text);
}

/* The word a console line names a choice by: the plain name in small letters, with '_' for
 * every run of other characters. */
static void choice_word(char *out, size_t size, const char *name) {
    size_t used = 0;
    int gap = 0;

    for (; name && *name && used + 2 < size; name++) {
        unsigned char c = (unsigned char)*name;
        if (isalnum(c)) {
            if (gap && used > 0)
                out[used++] = '_';
            out[used++] = (char)tolower(c);
            gap = 0;
        } else {
            gap = 1;
        }
    }
    out[used] = 0;
}

static void number_text(char *out, size_t size, long long value) {
    snprintf(out, size, "%lld", value);
}

/* ---- Names ---- */

const char *x1_debug_member_name(int party_id) {
    static char names[AGWS_LAST + 1][40];

    if (party_id < MEMBER_FIRST || party_id > AGWS_LAST || party_id == MEMBER_UNUSED)
        return 0;
    plain_name(names[party_id], sizeof(names[party_id]), x1_MenuCharNameGet((unsigned int)party_id));
    return names[party_id][0] ? names[party_id] : 0;
}

int x1_debug_item_last_id(int category) {
    switch (category) {
    case ITEM_CATEGORY_ITEM: return ITEM_NAMES;
    case ITEM_CATEGORY_WEAPON: return WEAPON_NAMES;
    case ITEM_CATEGORY_BULLET: return AMMO_NAMES;
    case ITEM_CATEGORY_ACCESSORY: return ACCESSORY_NAMES;
    case ITEM_CATEGORY_EVENT: return EVENT_ITEM_NAMES;
    default: return 0;
    }
}

const char *x1_debug_item_name(int category, int id) {
    static char name[64];
    const char *raw;

    if (id < 1 || id > x1_debug_item_last_id(category))
        return 0;
    if (category == ITEM_CATEGORY_EVENT) {
        raw = x1_dataEvtItmNameGet(id);
    } else {
        /* The names of the other categories are tables of the battle overlay. */
        if (x1_overlay_current() != OVERLAY_FIELD)
            return 0;
        raw = x1_GetItemName(category, id);
    }
    if (!raw || strcmp(raw, "NULL") == 0)
        return 0;
    plain_name(name, sizeof(name), raw);
    return name[0] ? name : 0;
}

/* The save screen's place names (data\endou\savemap.bin, 70-byte records: the place and the
 * room, 33 bytes each, then the map number), read once into a copy of this file. */
#define SAVEMAP_RECORD 70
#define SAVEMAP_NAME 33
#define SAVEMAP_RECORDS 0x25

static unsigned char savemap[SAVEMAP_RECORD * SAVEMAP_RECORDS];
static int savemap_state; /* 0 not read, 1 read, -1 missing */

const char *x1_debug_place_name(int map_number) {
    static char name[2 * SAVEMAP_NAME + 4];
    int i;

    if (savemap_state == 0) {
        ZfsFile *file = x1_files_system() ? zfs_open(x1_files_system(), "data\\endou\\savemap.bin") : 0;
        savemap_state = -1;
        if (file) {
            int64_t size = zfs_size(file);
            if (size > (int64_t)sizeof(savemap))
                size = sizeof(savemap);
            if (size > 0 && zfs_read(file, 0, savemap, size) == Z_OK)
                savemap_state = 1;
            zfs_close(file);
        }
    }
    if (savemap_state != 1 || map_number < 0)
        return 0;
    for (i = 0; i < SAVEMAP_RECORDS; i++) {
        const unsigned char *record = savemap + i * SAVEMAP_RECORD;
        int id = (short)(record[2 * SAVEMAP_NAME] | (record[2 * SAVEMAP_NAME + 1] << 8));
        if (id == map_number) {
            char place[SAVEMAP_NAME + 1], room[SAVEMAP_NAME + 1];
            memcpy(place, record, SAVEMAP_NAME);
            memcpy(room, record + SAVEMAP_NAME, SAVEMAP_NAME);
            place[SAVEMAP_NAME] = room[SAVEMAP_NAME] = 0;
            plain_name(name, sizeof(name), place);
            plain_name(room, sizeof(room), room);
            if (room[0] && name[0])
                snprintf(name + strlen(name), sizeof(name) - strlen(name), ", %s", room);
            return name[0] ? name : 0;
        }
    }
    return 0;
}

unsigned int x1_debug_play_seconds(void) {
    XglClock record;
    XglClock reference = x1__CountTime;
    XglClock now;
    ZpDateTime wall;
    unsigned int base, start, current, seconds;
    unsigned int limit = (5 - 1) * SECONDS_PER_DAY + 3 * 3600 + 59 * 60 + 59;

    /* PartyTimeUpDate without its writes: the record plus the wall time since the reference
     * reading, from the same calendar as xglClockRead. */
    memcpy(&record, x1_SaveData + X1_SAVE_PLAY_TIME, sizeof(record));
    zp_wall_clock(&wall);
    memset(&now, 0, sizeof(now));
    now.year = (unsigned short)(wall.year < 2000 ? 2000 : wall.year > 2099 ? 2099 : wall.year);
    now.month = (unsigned char)wall.month;
    now.day = (unsigned char)wall.day;
    now.hour = (unsigned char)wall.hour;
    now.minute = (unsigned char)wall.minute;
    now.second = (unsigned char)(wall.second > 59 ? 59 : wall.second);
    base = x1_xglClockDayTime2UInt(&record);
    start = x1_xglClockDayTime2UInt(&reference);
    current = x1_xglClockDayTime2UInt(&now);
    seconds = base + (current > start && reference.year != 0 ? current - start : 0);
    return seconds > limit ? limit : seconds;
}

/* ---- The gate ---- */

static int sInGate;
static int sGateTaken;

int x1_debug_gate_pending(void) {
    return zdbg_actions_pending_count() > 0;
}

int x1_debug_gate(void) {
    sInGate = 1;
    sGateTaken = 0;
    zdbg_actions_run_pending(ZDBG_AT_GAME_GATE);
    sInGate = 0;
    return sGateTaken;
}

const char *x1_debug_gate_wait_reason(void) {
    if (x1_overlay_current() != OVERLAY_FIELD)
        return "x1.debug.wait.not_field";
    switch (x1_GameLoopState.kind) {
    case GAME_MODE_CF_MAIN: break;
    case GAME_MODE_CF_EVENT: return "x1.debug.wait.event";
    case GAME_MODE_BATTLE: return "x1.debug.wait.battle";
    case GAME_MODE_INIT: return "x1.debug.wait.not_field";
    default: return "x1.debug.wait.menu";
    }
    if (x1_GameLoopState.controlled_actor == 0)
        return "x1.debug.wait.no_player";
    if ((x1_GameLoopState.flags & GAME_FLAG_ENTERED_SCRIPT) ||
        (x1_GameLoopState.flags_wide & (GAME_FLAG_NO_TALK_POINT | GAME_FLAG_ACTOR_LOOK_AT | GAME_FLAG_ACTOR_HOLD)))
        return "x1.debug.wait.script";
    return 0;
}

/* The actions' condition at the gate: an action that took the frame (a travel, a battle, the
 * save screen) leaves the next ones for the next time the field reaches its gate. */
static const char *at_gate(void *user) {
    (void)user;
    if (!sInGate)
        return "x1.debug.wait.gate";
    if (sGateTaken)
        return "x1.debug.wait.taken";
    return 0;
}

const char *x1_debug_at_gate(void *user) {
    return at_gate(user);
}

void x1_debug_gate_take(void) {
    sGateTaken = 1;
}

/* ---- Choices ---- */

typedef struct ChoiceList {
    ZdbgChoice *entries;
    char (*words)[40];
    char (*labels)[80];
    int count;
} ChoiceList;

static int copy_choices(const ChoiceList *list, ZdbgChoice *out, int max) {
    int i;
    for (i = 0; i < list->count && i < max; i++)
        out[i] = list->entries[i];
    return list->count;
}

/* The scenes of the pack: the field places cfNNNN and the events evNNNN that have a resource
 * script (data\scene\cfNNNN.txt, RES_getScenePath), found once. */
#define SCENE_CHOICES_MAX 1200
static ZdbgChoice sceneEntries[SCENE_CHOICES_MAX];
static char sceneWords[SCENE_CHOICES_MAX][40];
static ChoiceList sceneList = {sceneEntries, sceneWords, 0, -1};

static int scene_choices(void *user, ZdbgChoice *out, int max) {
    (void)user;
    if (sceneList.count < 0) {
        ZfsSystem *fs = x1_files_system();
        int kind, number;
        sceneList.count = 0;
        for (kind = 0; kind < 2 && fs; kind++) {
            for (number = 0; number <= 9999 && sceneList.count < SCENE_CHOICES_MAX; number++) {
                char path[64];
                ZfsFile *file;
                snprintf(path, sizeof(path), "data\\scene\\%s%04d.txt", kind ? "ev" : "cf", number);
                file = zfs_open(fs, path);
                if (!file)
                    continue;
                zfs_close(file);
                snprintf(sceneWords[sceneList.count], sizeof(sceneWords[0]), "%s%04d", kind ? "ev" : "cf", number);
                sceneEntries[sceneList.count].value = (kind ? 0x10000000 : 0) + number;
                sceneEntries[sceneList.count].name = sceneWords[sceneList.count];
                sceneEntries[sceneList.count].label = 0;
                sceneList.count++;
            }
        }
    }
    return copy_choices(&sceneList, out, max);
}

/* Party members by the main menu's names. With_none adds "keep" (0) first. */
static ZdbgChoice memberEntries[AGWS_LAST + 2];
static char memberWords[AGWS_LAST + 2][40];
static char memberLabels[AGWS_LAST + 2][80];

static int fill_members(ZdbgChoice *out, int max, int last, int with_none) {
    int count = 0, id;

    if (with_none) {
        snprintf(memberWords[0], sizeof(memberWords[0]), "keep");
        snprintf(memberLabels[0], sizeof(memberLabels[0]), "%s", zstr_get("x1.debug.choice.keep"));
        memberEntries[0].value = 0;
        memberEntries[0].name = memberWords[0];
        memberEntries[0].label = memberLabels[0];
        count = 1;
    }
    for (id = MEMBER_FIRST; id <= last; id++) {
        const char *name = x1_debug_member_name(id);
        if (!name)
            continue;
        choice_word(memberWords[count], sizeof(memberWords[0]), name);
        snprintf(memberLabels[count], sizeof(memberLabels[0]), "%s", name);
        memberEntries[count].value = id;
        memberEntries[count].name = memberWords[count];
        memberEntries[count].label = memberLabels[count];
        count++;
    }
    for (id = 0; id < count && id < max; id++)
        out[id] = memberEntries[id];
    return count;
}

static int friend_choices(void *user, ZdbgChoice *out, int max) {
    (void)user;
    return fill_members(out, max, MEMBER_LAST_FRIEND, 0);
}

static int friend_or_none_choices(void *user, ZdbgChoice *out, int max) {
    (void)user;
    return fill_members(out, max, MEMBER_LAST_FRIEND, 1);
}

static int character_choices(void *user, ZdbgChoice *out, int max) {
    (void)user;
    return fill_members(out, max, MEMBER_LAST_CHARACTER, 0);
}

static int battle_member_choices(void *user, ZdbgChoice *out, int max) {
    (void)user;
    return fill_members(out, max, MEMBER_LAST_CHARACTER, 1);
}

static const ZdbgChoice categoryChoices[] = {
    {ITEM_CATEGORY_ITEM, "item", 0},
    {ITEM_CATEGORY_WEAPON, "weapon", 0},
    {ITEM_CATEGORY_BULLET, "ammo", 0},
    {ITEM_CATEGORY_ACCESSORY, "accessory", 0},
    {ITEM_CATEGORY_EVENT, "event_item", 0},
};

static int category_choices(void *user, ZdbgChoice *out, int max) {
    int i, count = (int)(sizeof(categoryChoices) / sizeof(categoryChoices[0]));
    (void)user;
    for (i = 0; i < count && i < max; i++)
        out[i] = categoryChoices[i];
    return count;
}

static const ZdbgChoice minigameChoices[] = {
    {12, "agws", 0},
    {13, "card", 0},
    {14, "casino", 0},
    {15, "drill", 0},
};

static int minigame_choices(void *user, ZdbgChoice *out, int max) {
    int i, count = (int)(sizeof(minigameChoices) / sizeof(minigameChoices[0]));
    (void)user;
    for (i = 0; i < count && i < max; i++)
        out[i] = minigameChoices[i];
    return count;
}

int x1_debug_scene_choices(ZdbgChoice *out, int max) {
    return scene_choices(0, out, max);
}

int x1_debug_character_choices(ZdbgChoice *out, int max) {
    return character_choices(0, out, max);
}

int x1_debug_battle_member_choices(ZdbgChoice *out, int max) {
    return battle_member_choices(0, out, max);
}

/* ---- Travel ---- */

/* The field place a travel left, for the way back from an event. */
static int sOriginScene = -1, sOriginEntrance;

int x1_debug_travel_origin(int *scene, int *entrance) {
    if (sOriginScene < 0)
        return 0;
    *scene = sOriginScene;
    *entrance = sOriginEntrance;
    return 1;
}

static int run_travel(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char scene[16], entrance[16];
    const char *args[2] = {scene, entrance};
    int id = values[0];
    (void)user;
    (void)texts;
    snprintf(scene, sizeof(scene), "%s%04d", (id & 0x10000000) ? "ev" : "cf", (id & 0x0FFFFFFF) % 10000);
    number_text(entrance, sizeof(entrance), values[1]);
    if (!(x1_GameLoopState.current_event_id & 0x10000000)) {
        sOriginScene = x1_GameLoopState.current_event_id;
        sOriginEntrance = x1_GameLoopState.entrance;
    }
    /* What the debug menu's Run CF and Run event rows do: the jump of the scripts, which stops the
     * sounds and the movie, keeps the entrance unless it is -1 and loads the scene. */
    x1_Java_xeno_util_Runtime_jump_sub(id, values[1]);
    number_text(entrance, sizeof(entrance), x1_GameLoopState.entrance);
    sGateTaken = 1;
    result_text(result, size, values[1] < 0 ? "x1.debug.travel.done_keep" : "x1.debug.travel.done", args, 2);
    return Z_OK;
}

/* The maps of the game's map table (MapGetName) whose model is in the pack, found once. The
 * original debug menu's Change map row steps through the same numbers. */
#define MAP_CHOICES_MAX 400
#define MAP_ENTRANCE_KIND 0x201   /* map_1.c's MAP_ENTRANCE_DATA_KIND */
#define MAP_ENTRANCE_BASE 0x8000  /* map_1.c's MAP_ENTRANCE_ID_BASE */
#define MAP_ENTRANCE_SEARCH 64
#define MAP_NUMBERS 2000 /* the numbers the debug menu's row steps through (MAP_COUNT, src/main/game_debug_menu.h) */
static ZdbgChoice mapEntries[MAP_CHOICES_MAX];
static char mapWords[MAP_CHOICES_MAX][40];
static ChoiceList mapList = {mapEntries, mapWords, 0, -1};

static int map_choices(void *user, ZdbgChoice *out, int max) {
    (void)user;
    if (mapList.count < 0) {
        ZfsSystem *fs = x1_files_system();
        int number;
        mapList.count = 0;
        for (number = 0; number < MAP_NUMBERS && fs && mapList.count < MAP_CHOICES_MAX; number++) {
            const char *name = x1_MapGetName(number);
            char path[64];
            ZfsFile *file;
            if (name == 0 || name[0] == 0)
                continue;
            snprintf(path, sizeof(path), "data\\map\\%s.lex", name);
            file = zfs_open(fs, path);
            if (!file)
                continue;
            zfs_close(file);
            snprintf(mapWords[mapList.count], sizeof(mapWords[0]), "%s", name);
            mapEntries[mapList.count].value = number;
            mapEntries[mapList.count].name = mapWords[mapList.count];
            mapEntries[mapList.count].label = 0;
            mapList.count++;
        }
    }
    return copy_choices(&mapList, out, max);
}

int x1_debug_map_choices(ZdbgChoice *out, int max) {
    return map_choices(0, out, max);
}

/* What the original debug menu's Change map row does: the map is loaded into the scene that runs,
 * whose script and characters stay. Maps that no scene loads (Miltia, the Uzuki house) can be
 * seen this way only. */
static int run_map(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char number[16];
    const char *name = x1_MapGetName(values[0]);
    const char *args[2] = {name ? name : "?", number};
    (void)user;
    (void)texts;
    snprintf(number, sizeof(number), "%d", values[0]);
    x1_MapChange(values[0]);
    /* The original left the player where the old map had them, mostly off the new map's floor.
     * The player goes to the entrance asked for, or to the first one the map has, placed as
     * MapChangeResource places them. */
    {
        Actor *player = x1_GameLoopState.controlled_actor;
        const LayoutHeader *header = 0;
        int entrance = values[1];
        if (entrance >= 0)
            header = x1_UnduDataGetHeader(MAP_ENTRANCE_KIND, MAP_ENTRANCE_BASE + (unsigned int)entrance);
        for (entrance = 0; header == 0 && entrance < MAP_ENTRANCE_SEARCH; entrance++)
            header = x1_UnduDataGetHeader(MAP_ENTRANCE_KIND, MAP_ENTRANCE_BASE + (unsigned int)entrance);
        if (header != 0 && player != 0) {
            player->position.x = header->locator.x;
            player->position.y = header->locator.y;
            player->position.z = header->locator.z;
            player->rotation.y = header->locator.w;
            player->target_angle = header->locator.w;
        }
    }
    sGateTaken = 1;
    result_text(result, size, "x1.debug.map.done", args, 2);
    return Z_OK;
}

/* ---- Minigame ---- */

#define MINIGAME_AGWS 12
#define MINIGAME_CARD 13
#define MINIGAME_CASINO 14
#define MINIGAME_DRILL 15
#define SCENE_DRILL 0xA0

static int run_minigame(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int game = values[0];
    char name[64];
    const char *args[1] = {name};
    (void)user;
    (void)texts;

    if (game == MINIGAME_DRILL) {
        if (x1_GameLoopState.current_event_id != SCENE_DRILL) {
            if (!(x1_GameLoopState.current_event_id & 0x10000000)) {
                sOriginScene = x1_GameLoopState.current_event_id;
                sOriginEntrance = x1_GameLoopState.entrance;
            }
            x1_GameLoopState.user_word = x1_GameLoopState.current_event_id;
            if (x1_GameLoopState.controlled_actor != 0)
                x1_GameLoopState.user_position = x1_GameLoopState.controlled_actor->position;
        }
        x1_Java_xeno_util_Runtime_jump_sub(SCENE_DRILL, 1);
        sGateTaken = 1;
        result_text(result, size, "x1.debug.minigame.drill_started", 0, 0);
        return Z_OK;
    }
    if (game == MINIGAME_AGWS || game == MINIGAME_CARD || game == MINIGAME_CASINO) {
        VMSlot arg, res;
        const char *key = game == MINIGAME_AGWS   ? "x1.debug.minigame.agws"
                          : game == MINIGAME_CARD ? "x1.debug.minigame.card"
                                                  : "x1.debug.minigame.casino";

        memset(&arg, 0, sizeof(arg));
        memset(&res, 0, sizeof(res));
        arg.i = game;
        x1_Java_xeno_util_Runtime_minigameExec__I(0, &arg, &res);
        sGateTaken = 1;
        snprintf(name, sizeof(name), X1_DEBUG_KEY_ARG "%s", key);
        result_text(result, size, "x1.debug.minigame.returned", args, 1);
        return Z_OK;
    }
    return Z_ERROR_INVALID_ARGUMENT;
}

/* ---- Battle ---- */

/* The character of attack slot slot raised to level: an A.G.W.S. is raised through its pilot,
 * as the port's battle entry does. */
static void battle_level_set(PartyDataPrefix *party, int slot, int level) {
    int chara = party->attack_slots[slot].party_id;

    if (chara >= AGWS_FIRST)
        chara = X1_OVERLAY_CALL(1, x1_unitAgwsPilotGet)(chara);
    if (chara >= MEMBER_FIRST && chara <= MEMBER_LAST_CHARACTER)
        X1_OVERLAY_CALL(1, x1_calcLvSet)(chara, level);
}

static int run_battle(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int think = values[0], set = values[1], level = values[2];
    int party[3] = {values[3], values[4], values[5]};
    int map = values[6];
    PartyDataPrefix *data = x1_PartyDataGet();
    char path[64], a[16], b[16], c[40];
    const char *args[3] = {a, b, c};
    ZfsFile *file;
    int slot, outcome;
    (void)user;
    (void)texts;

    number_text(a, sizeof(a), think);
    number_text(b, sizeof(b), set);
    snprintf(path, sizeof(path), "data\\yamamoto\\think\\think%03d.bin", think);
    file = x1_files_system() ? zfs_open(x1_files_system(), path) : 0;
    if (!file) {
        result_text(result, size, "x1.debug.battle.no_think", args, 1);
        return Z_ERROR_NOT_FOUND;
    }
    zfs_close(file);
    for (slot = 0; slot < 3; slot++) {
        if (party[slot] > 0 && !x1_PartyFriendCheck(party[slot]) && party[slot] <= MEMBER_LAST_FRIEND) {
            const char *name = x1_debug_member_name(party[slot]);
            args[0] = name ? name : a;
            result_text(result, size, "x1.debug.battle.not_friend", args, 1);
            return Z_ERROR_INVALID_ARGUMENT;
        }
    }
    /* What the battle configuration screen leaves set when it starts a battle, then the debug
     * menu's Run battle row (control_entry.c, x1_ControlBattleRun). */
    X1_OVERLAY_CALL(1, x1_thinkNoSet)(think);
    X1_OVERLAY_CALL(1, x1_monsSetNoSet)(set);
    X1_OVERLAY_CALL(1, x1_mapNoSet)(map);
    X1_OVERLAY_CALL(1, x1_cfEncountSet)(0);
    X1_OVERLAY_CALL(1, x1_cfEventSet)(0);
    for (slot = 0; slot < 3; slot++) {
        if (party[slot] > 0)
            X1_OVERLAY_CALL(1, x1_plUnitTblSet)(slot, party[slot], data->attack_slots[slot].attack_position);
    }
    X1_OVERLAY_CALL(1, x1_debugBattleSwitchSet)(values[7], values[8], values[9]);
    if (values[10]) {
        X1_OVERLAY_CALL(1, x1_debugItemSet)();
        X1_OVERLAY_CALL(1, x1_debugEtherSet)();
        X1_OVERLAY_CALL(1, x1_debugSkillSet)();
        X1_OVERLAY_CALL(1, x1_debugEquSet)();
    }
    if (level > 0) {
        for (slot = 0; slot < 3; slot++)
            battle_level_set(data, slot, level);
        x1_CharactorAllRecovery();
        x1_AgwsAllRecovery();
    }
    x1_battle_pilot_enable(values[11]);
    X1_OVERLAY_CALL(1, x1_dataThinkLoad)(think);
    X1_OVERLAY_CALL(1, x1_thinkFileSet)(0, 0);
    zlog_write(log_channel(), ZLOG_INFO, "x1.battle: battle %d.%d starts", think, set);
    x1_run_report_battle_begin(think, set, 0);
    /* The field's way into a battle when the player touches an enemy (GameModeCfMain): the whole
     * field is kept (the actors with their places, the effects, the hidden map parts) and
     * brought back after it, so the player stands where they stood. The debug menu's Run battle
     * row keeps only the light state (GameStateSave), and the battle reuses the actor records,
     * so after it the player stood at the battle's places; a story battle of a script
     * (Runtime.execBattle) rebuilds the actors and leaves their places to the script. The steps
     * that belong to the touched enemy (its script methods, Enemy_After_Battle) have no enemy
     * here and are left out, and a lost battle does not end the game, as for a battle whose
     * encounter allows a loss. */
    x1_Game_Data_Push();
    x1_GameLoopState.kind = GAME_MODE_BATTLE;
    x1_nmlModelSendSignalStartBattle();
    x1_xglSoundStreamStop(0);
    x1_Vibration_Stop();
    X1_OVERLAY_CALL(1, x1_battleProc)();
    x1_GameLoopState.frame_countdown = 0;
    x1_GameLoopState.flags |= GAME_FLAG_BATTLE;
    x1_MSG_init();
    x1_TWSYS_init();
    x1_Vibration_Stop();
    x1_GameLoopState.map = 0;
    x1_battle_pilot_enable(0);
    outcome = X1_OVERLAY_CALL(1, x1_battleRetCodeGet)();
    x1_run_report_battle_end(outcome);
    sGateTaken = 1;
    if (x1_GameLoopState.flags & GAME_FLAG_EXIT) {
        /* The battle's debug abort: the game loop ends, as after the field's own battle. */
        result_text(result, size, "x1.debug.battle.aborted", args, 2);
        return Z_OK;
    }
    x1_Game_Data_Pop();
    x1_xglFontLoad(1, 0);
    x1_WindowTexLoad(0, 0);
    if (x1_GameLoopState.kind == GAME_MODE_CF_MAIN && x1_GameLoopState.controlled_actor) {
        x1_GameLoopState.controlled_actor->flash_timer = BATTLE_RETURN_FLASH_FRAMES;
        x1_Actor_LookAt_Init(x1_actor);
        x1_MAP_updateUnit();
    }
    snprintf(c, sizeof(c), X1_DEBUG_KEY_ARG "%s",
             outcome == 1   ? "x1.debug.battle.won"
             : outcome == 2 ? "x1.debug.battle.lost"
             : outcome == 3 ? "x1.debug.battle.escaped"
                            : "x1.debug.battle.ended");
    result_text(result, size, "x1.debug.battle.done", args, 3);
    return Z_OK;
}

/* ---- Party ---- */

/* The members of the attack line as the game reads it (PartyAttackerGet): up to the first empty
 * slot. A change keeps the line without gaps, so that every member the slots hold is seen. */
static int attack_line_count(const PartyDataPrefix *data) {
    int count = 0;
    while (count < 3 && data->attack_slots[count].party_id != 0)
        count++;
    return count;
}

static const char *member_or_number(int id, char *number, size_t size) {
    const char *name = x1_debug_member_name(id);
    if (name)
        return name;
    number_text(number, size, id);
    return number;
}

static int run_party_member(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int id = values[0], join = values[1];
    char number[16];
    const char *args[1] = {member_or_number(id, number, sizeof(number))};
    (void)user;
    (void)texts;

    if (join) {
        /* Runtime.setFriend */
        x1_PartyFriendOn(id);
        result_text(result, size, "x1.debug.party.joined", args, 1);
        return Z_OK;
    }
    if (x1_PartyAttackerCheck(id)) {
        result_text(result, size, "x1.debug.party.in_line", args, 1);
        return Z_ERROR_BUSY;
    }
    /* Runtime.resetFriend */
    x1_PartyFriendOff(id);
    result_text(result, size, "x1.debug.party.left", args, 1);
    return Z_OK;
}

static int run_party_attack(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    PartyDataPrefix *data = x1_PartyDataGet();
    int slot = values[0] - 1, id = values[1];
    int old = data->attack_slots[slot].party_id;
    int position = data->attack_slots[slot].attack_position;
    char number[16], slot_text[8];
    const char *args[2] = {slot_text, member_or_number(id ? id : old, number, sizeof(number))};
    int other;
    (void)user;
    (void)texts;

    number_text(slot_text, sizeof(slot_text), slot + 1);
    if (id == 0) {
        if (old != 0 && slot != attack_line_count(data) - 1) {
            result_text(result, size, "x1.debug.party.line_gap", args, 2);
            return Z_ERROR_BUSY;
        }
        if (old != 0 && attack_line_count(data) <= 1) {
            result_text(result, size, "x1.debug.party.line_empty", args, 2);
            return Z_ERROR_BUSY;
        }
        if (old != 0 && x1_PartyLeaderCheck(old)) {
            result_text(result, size, "x1.debug.party.leader_out", args, 2);
            return Z_ERROR_BUSY;
        }
        x1_PartyAttackerSet(slot, 0, 0);
        result_text(result, size, "x1.debug.party.slot_emptied", args, 2);
        return Z_OK;
    }
    if (slot > attack_line_count(data)) {
        result_text(result, size, "x1.debug.party.line_gap", args, 2);
        return Z_ERROR_BUSY;
    }
    for (other = 0; other < 3; other++) {
        if (other != slot && data->attack_slots[other].party_id == id) {
            result_text(result, size, "x1.debug.party.already_in_line", args, 2);
            return Z_ERROR_BUSY;
        }
    }
    if (old != 0 && old != id && x1_PartyLeaderCheck(old)) {
        result_text(result, size, "x1.debug.party.leader_out", args, 2);
        return Z_ERROR_BUSY;
    }
    /* An empty slot takes the first formation position that no other slot holds. */
    if (position <= 0) {
        for (position = 1; position < 6 && x1_PartyAttackPosCheck(position); position++) {
        }
    }
    if (x1_PartyAttackerSet(slot, id, position) != 0) {
        result_text(result, size, "x1.debug.party.not_friend", args, 2);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    result_text(result, size, "x1.debug.party.slot_set", args, 2);
    return Z_OK;
}

static int run_party_leader(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int id = values[0];
    char number[16];
    const char *args[1] = {member_or_number(id, number, sizeof(number))};
    int mask;
    (void)user;
    (void)texts;

    /* The character menu's leader change: the menu reads the story position when it opens, then
     * asks MenuCharLeaderMask, then PartyLeaderSet. The field's player model follows, as after
     * the debug menu's Change leader row. */
    x1_MenuScenarioNo = x1_MenuScenarioNoGet();
    mask = x1_MenuCharLeaderMask((unsigned short)id);
    if (mask == 1) {
        result_text(result, size, "x1.debug.party.leader_story", args, 1);
        return Z_ERROR_BUSY;
    }
    if (mask == 2) {
        result_text(result, size, "x1.debug.party.leader_not_in_line", args, 1);
        return Z_ERROR_BUSY;
    }
    if (mask == 3) {
        result_text(result, size, "x1.debug.party.leader_already", args, 1);
        return Z_OK;
    }
    x1_PartyLeaderSet(id);
    x1_GameCfPlayerLoadResource(0);
    sGateTaken = 1;
    result_text(result, size, "x1.debug.party.leader_set", args, 1);
    return Z_OK;
}

/* ---- Character ---- */

static int run_level(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int id = values[0], level = values[1];
    MenuUnitOrg *org = (MenuUnitOrg *)X1_OVERLAY_CALL(1, x1_dataUnitOrgGet)(id);
    char number[16], before[8], after[8];
    const char *args[3] = {member_or_number(id, number, sizeof(number)), before, after};
    (void)user;
    (void)texts;

    number_text(before, sizeof(before), org->level);
    if (level <= org->level) {
        number_text(after, sizeof(after), level);
        result_text(result, size, level == org->level ? "x1.debug.character.level_same" : "x1.debug.character.level_down",
                    args, level == org->level ? 2 : 3);
        return level == org->level ? Z_OK : Z_ERROR_UNSUPPORTED;
    }
    /* The settlement screen's level-up, one level at a time (calc.c, calcLvSet). */
    X1_OVERLAY_CALL(1, x1_calcLvSet)(id, level);
    number_text(after, sizeof(after), org->level);
    result_text(result, size, "x1.debug.character.level_done", args, 3);
    return Z_OK;
}

static int run_experience(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int id = values[0], amount = values[1];
    MenuUnitOrg *org = (MenuUnitOrg *)X1_OVERLAY_CALL(1, x1_dataUnitOrgGet)(id);
    MenuPlayerRecord *player = (MenuPlayerRecord *)(void *)X1_OVERLAY_CALL(1, x1_dataPlChaGet)(id);
    int learned[LEVEL_UP_RESULT_WORDS];
    char number[16], gained[16], level[8];
    const char *args[3] = {member_or_number(id, number, sizeof(number)), gained, level};
    (void)user;
    (void)texts;

    /* A battle's share as calcResultSub gives it, then calcLvUp spends it. */
    memset(learned, 0, sizeof(learned));
    player->exp += amount;
    if (player->exp > EXP_MAX)
        player->exp = EXP_MAX;
    X1_OVERLAY_CALL(1, x1_calcLvUp)(id, amount, (char *)learned);
    number_text(gained, sizeof(gained), amount);
    number_text(level, sizeof(level), org->level);
    result_text(result, size, "x1.debug.character.exp_done", args, 3);
    return Z_OK;
}

static int run_points(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int id = values[0];
    MenuPlayerRecord *player = (MenuPlayerRecord *)(void *)X1_OVERLAY_CALL(1, x1_dataPlChaGet)(id);
    char number[16], t[8], e[8], s[8];
    const char *args[4] = {member_or_number(id, number, sizeof(number)), t, e, s};
    (void)user;
    (void)texts;

    /* The running totals of calcResultSub, with its cap. */
    if (values[1] >= 0)
        player->points = values[1] > POINTS_MAX ? POINTS_MAX : values[1];
    if (values[2] >= 0)
        player->etherPoints = values[2] > POINTS_MAX ? POINTS_MAX : values[2];
    if (values[3] >= 0)
        player->skillPoints = values[3] > POINTS_MAX ? POINTS_MAX : values[3];
    number_text(t, sizeof(t), player->points);
    number_text(e, sizeof(e), player->etherPoints);
    number_text(s, sizeof(s), player->skillPoints);
    result_text(result, size, "x1.debug.character.points_done", args, 4);
    return Z_OK;
}

static int run_hp(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int id = values[0];
    MenuUnitOrg *org = (MenuUnitOrg *)X1_OVERLAY_CALL(1, x1_dataUnitOrgGet)(id);
    int attack[4], defense[4];
    const MenuUnitOrg *total;
    char number[16], hp[24], ep[24];
    const char *args[3] = {member_or_number(id, number, sizeof(number)), hp, ep};
    (void)user;
    (void)texts;

    /* The maxima the menus show: the record with the equipment (calcTotalParaMenu), which
     * CharactorAllRecovery restores to. */
    total = (const MenuUnitOrg *)(const void *)X1_OVERLAY_CALL(1, x1_calcTotalParaMenu)(id, attack, defense);
    if (values[1] >= 0)
        org->hp = (short)(values[1] > total->maxHp ? total->maxHp : values[1]);
    if (values[2] >= 0)
        org->ep = (short)(values[2] > total->maxEp ? total->maxEp : values[2]);
    snprintf(hp, sizeof(hp), "%d/%d", org->hp, total->maxHp);
    snprintf(ep, sizeof(ep), "%d/%d", org->ep, total->maxEp);
    result_text(result, size, "x1.debug.character.hp_done", args, 3);
    return Z_OK;
}

static int run_recover(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)values;
    (void)texts;
    /* What a save point's recovery does. */
    x1_CharactorAllRecovery();
    x1_AgwsAllRecovery();
    result_text(result, size, "x1.debug.character.recovered", 0, 0);
    return Z_OK;
}

/* ---- Money and items ---- */

static int run_money(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int now = x1_dataMoneyBoxChk(), wanted = values[0];
    char before[16], after[16];
    const char *args[2] = {before, after};
    (void)user;
    (void)texts;

    number_text(before, sizeof(before), now);
    if (wanted > now)
        x1_dataMoneyBoxInc(wanted - now);
    else if (wanted < now)
        x1_dataMoneyBoxDec(now - wanted);
    number_text(after, sizeof(after), x1_dataMoneyBoxChk());
    result_text(result, size, "x1.debug.money.done", args, 2);
    return Z_OK;
}

/* The menus' encoding of an item: their category in the high half, the id in the low half. */
static unsigned int menu_index(int category, int id) {
    int menu_category;
    switch (category) {
    case ITEM_CATEGORY_ITEM: menu_category = MENU_CATEGORY_ITEM; break;
    case ITEM_CATEGORY_WEAPON: menu_category = MENU_CATEGORY_WEAPON; break;
    case ITEM_CATEGORY_BULLET: menu_category = MENU_CATEGORY_BULLET; break;
    case ITEM_CATEGORY_ACCESSORY: menu_category = MENU_CATEGORY_ACCESSORY; break;
    default: menu_category = MENU_CATEGORY_EVENT_ITEM; break;
    }
    return ((unsigned int)menu_category << MENU_ENTRY_CATEGORY_SHIFT) | (unsigned int)id;
}

static int run_give_item(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int category = values[0], id = values[1], count = values[2];
    const char *name = x1_debug_item_name(category, id);
    char label[80], before[8], after[8];
    const char *args[3] = {label, before, after};
    int i;
    (void)user;
    (void)texts;

    snprintf(label, sizeof(label), "%s", name ? name : "");
    number_text(before, sizeof(before), x1_dataBoxChk(category, id));
    if (!name) {
        snprintf(label, sizeof(label), "%d", id);
        result_text(result, size, "x1.debug.items.no_name", args, 1);
        return Z_ERROR_NOT_FOUND;
    }
    /* As the shop buys and sells: one call for each piece. */
    for (i = 0; i < count; i++)
        x1_MenuBoxInc(menu_index(category, id));
    for (i = 0; i > count; i--)
        x1_MenuBoxDec(menu_index(category, id));
    number_text(after, sizeof(after), x1_dataBoxChk(category, id));
    result_text(result, size, "x1.debug.items.done", args, 3);
    return Z_OK;
}

/* ---- Play time ---- */

static int run_play_time(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    XglClock *record = (XglClock *)(void *)(x1_SaveData + X1_SAVE_PLAY_TIME);
    unsigned int seconds = (unsigned int)(values[0] * 3600 + values[1] * 60 + values[2]);
    char text[24];
    const char *args[1] = {text};
    (void)user;
    (void)texts;

    /* The record holds the time as a date from 2000-01-01, as PartyTimeInit starts it. The new
     * reference reading is what the end of a pause takes. */
    x1_xglClockUInt2DayTime(record, seconds);
    x1_PartyTimeLimitCheck(record);
    x1_PartyTimePauseEnd();
    seconds = x1_xglClockDayTime2UInt(record);
    snprintf(text, sizeof(text), "%u:%02u:%02u", seconds / 3600, seconds / 60 % 60, seconds % 60);
    result_text(result, size, "x1.debug.play_time.done", args, 1);
    return Z_OK;
}

/* ---- Save ---- */

static int run_save(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)values;
    (void)texts;
    /* What the field does when Circle is pressed on a save point (checkTalkPoint). The screen
     * runs until the person leaves it, saved or not. */
    x1_GameSaveScreenOpen();
    sGateTaken = 1;
    result_text(result, size, "x1.debug.save.closed", 0, 0);
    return Z_OK;
}

/* ---- Registration ---- */

static void add(const char *id, const char *label_key, const char *help_key, const ZdbgParam *params, int count,
                int (*run)(void *, const int *, const char *const *, char *, size_t), unsigned flags) {
    ZdbgActionDesc a;

    memset(&a, 0, sizeof(a));
    a.id = id;
    a.label_key = label_key;
    a.help_key = help_key;
    a.audience = ZDBG_FOR_TESTER;
    a.params = params;
    a.param_count = count;
    a.safe_point = ZDBG_AT_GAME_GATE;
    a.unavailable = at_gate;
    a.run = run;
    a.flags = ZDBG_CHANGES_GAME | flags;
    zdbg_add_action(&a);
}

void x1_debug_actions_register(void) {
    static const ZdbgParam travel[] = {
        {"scene", ZDBG_PARAM_CHOICE, 0, 0, 210, scene_choices},
        {"entrance", ZDBG_PARAM_INT, -1, 0x7FFF, 0, 0},
    };
    static const ZdbgParam map[] = {
        {"map", ZDBG_PARAM_CHOICE, 0, 0, 0, map_choices},
        {"entrance", ZDBG_PARAM_INT, -1, 0x7FFF, -1, 0},
    };
    static const ZdbgParam minigame[] = {
        {"game", ZDBG_PARAM_CHOICE, 0, 0, MINIGAME_AGWS, minigame_choices},
    };
    static const ZdbgParam battle[] = {
        {"think", ZDBG_PARAM_INT, 0, 99, 1, 0},
        {"set", ZDBG_PARAM_INT, 0, 99, 1, 0},
        {"level", ZDBG_PARAM_INT, 0, 99, 0, 0},
        {"member1", ZDBG_PARAM_CHOICE, 0, 0, 0, battle_member_choices},
        {"member2", ZDBG_PARAM_CHOICE, 0, 0, 0, battle_member_choices},
        {"member3", ZDBG_PARAM_CHOICE, 0, 0, 0, battle_member_choices},
        {"map", ZDBG_PARAM_INT, 0, 99, 1, 0},
        {"invincible_party", ZDBG_PARAM_BOOL, 0, 0, 0, 0},
        {"invincible_enemies", ZDBG_PARAM_BOOL, 0, 0, 0, 0},
        {"one_hit", ZDBG_PARAM_BOOL, 0, 0, 0, 0},
        {"kit", ZDBG_PARAM_BOOL, 0, 0, 0, 0},
        {"pilot", ZDBG_PARAM_BOOL, 0, 0, 0, 0},
    };
    static const ZdbgParam member[] = {
        {"member", ZDBG_PARAM_CHOICE, 0, 0, 3, friend_choices},
        {"join", ZDBG_PARAM_BOOL, 0, 0, 1, 0},
    };
    static const ZdbgParam attack[] = {
        {"slot", ZDBG_PARAM_INT, 1, 3, 1, 0},
        {"member", ZDBG_PARAM_CHOICE, 0, 0, 0, friend_or_none_choices},
    };
    static const ZdbgParam leader[] = {
        {"member", ZDBG_PARAM_CHOICE, 0, 0, 3, friend_choices},
    };
    static const ZdbgParam level[] = {
        {"character", ZDBG_PARAM_CHOICE, 0, 0, 3, character_choices},
        {"level", ZDBG_PARAM_INT, 2, 99, 10, 0},
    };
    static const ZdbgParam experience[] = {
        {"character", ZDBG_PARAM_CHOICE, 0, 0, 3, character_choices},
        {"amount", ZDBG_PARAM_INT, 1, EXP_MAX, 100, 0},
    };
    static const ZdbgParam points[] = {
        {"character", ZDBG_PARAM_CHOICE, 0, 0, 3, character_choices},
        {"tech", ZDBG_PARAM_INT, -1, POINTS_MAX, -1, 0},
        {"ether", ZDBG_PARAM_INT, -1, POINTS_MAX, -1, 0},
        {"skill", ZDBG_PARAM_INT, -1, POINTS_MAX, -1, 0},
    };
    static const ZdbgParam hp[] = {
        {"character", ZDBG_PARAM_CHOICE, 0, 0, 3, character_choices},
        {"hp", ZDBG_PARAM_INT, -1, 9999, -1, 0},
        {"ep", ZDBG_PARAM_INT, -1, 99, -1, 0},
    };
    static const ZdbgParam money[] = {
        {"amount", ZDBG_PARAM_INT, 0, MONEY_BOX_MAX, 10000, 0},
    };
    static const ZdbgParam item[] = {
        {"category", ZDBG_PARAM_CHOICE, 0, 0, ITEM_CATEGORY_ITEM, category_choices},
        {"id", ZDBG_PARAM_INT, 1, DATA_BOX_SLOTS, 1, 0},
        {"count", ZDBG_PARAM_INT, -DATA_BOX_QUANTITY_MAX, DATA_BOX_QUANTITY_MAX, 1, 0},
    };
    static const ZdbgParam play_time[] = {
        {"hours", ZDBG_PARAM_INT, 0, PLAY_HOURS_MAX, 0, 0},
        {"minutes", ZDBG_PARAM_INT, 0, 59, 0, 0},
        {"seconds", ZDBG_PARAM_INT, 0, 59, 0, 0},
    };
#define COUNT(table) ((int)(sizeof(table) / sizeof((table)[0])))

    add("x1.travel", "x1.debug.action.travel", "x1.debug.action.travel.help", travel, COUNT(travel), run_travel, 0);
    add("x1.map", "x1.debug.action.map", "x1.debug.action.map.help", map, COUNT(map), run_map, 0);
    add("x1.minigame", "x1.debug.action.minigame", "x1.debug.action.minigame.help", minigame, COUNT(minigame),
        run_minigame, 0);
    add("x1.battle", "x1.debug.action.battle", "x1.debug.action.battle.help", battle, COUNT(battle), run_battle, 0);
    add("x1.party_member", "x1.debug.action.party_member", "x1.debug.action.party_member.help", member,
        COUNT(member), run_party_member, 0);
    add("x1.party_attack", "x1.debug.action.party_attack", "x1.debug.action.party_attack.help", attack,
        COUNT(attack), run_party_attack, 0);
    add("x1.party_leader", "x1.debug.action.party_leader", "x1.debug.action.party_leader.help", leader,
        COUNT(leader), run_party_leader, 0);
    add("x1.level", "x1.debug.action.level", "x1.debug.action.level.help", level, COUNT(level), run_level, 0);
    add("x1.experience", "x1.debug.action.experience", "x1.debug.action.experience.help", experience,
        COUNT(experience), run_experience, 0);
    add("x1.points", "x1.debug.action.points", "x1.debug.action.points.help", points, COUNT(points), run_points, 0);
    add("x1.hp", "x1.debug.action.hp", "x1.debug.action.hp.help", hp, COUNT(hp), run_hp, 0);
    add("x1.recover", "x1.debug.action.recover", "x1.debug.action.recover.help", 0, 0, run_recover, 0);
    add("x1.money", "x1.debug.action.money", "x1.debug.action.money.help", money, COUNT(money), run_money, 0);
    add("x1.give_item", "x1.debug.action.give_item", "x1.debug.action.give_item.help", item, COUNT(item),
        run_give_item, 0);
    add("x1.play_time", "x1.debug.action.play_time", "x1.debug.action.play_time.help", play_time,
        COUNT(play_time), run_play_time, 0);
    add("x1.save", "x1.debug.action.save", "x1.debug.action.save.help", 0, 0, run_save, 0);
#undef COUNT
    x1_debug_actions2_register();
}
